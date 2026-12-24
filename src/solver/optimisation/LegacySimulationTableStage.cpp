// Copyright 2007-2026, RTE (https://www.rte-france.com)
// SPDX-License-Identifier: MPL-2.0

#include "antares/solver/optimisation/LegacySimulationTableSnapshot.h"
#include "antares/solver/optimisation/opt_fonctions.h"
#include "antares/solver/optimisation/simplex/LpFiller.h"
#include "antares/solver/simulation/sim_structure_probleme_economique.h"

namespace Antares::Optimization
{

void DumpSimulationTableStage(IO::Outputs::OptimisationsSimulationTable* tables,
                              IO::Outputs::Stage stage,
                              PROBLEME_HEBDO& problemeHebdo)
{
    if (tables == nullptr)
    {
        return;
    }

    // nullptr when the user did not select this stage.
    auto* table = tables->tableForStage(stage);
    if (table == nullptr)
    {
        return;
    }

    // The whole week is one block here: post-processing runs once the week is
    // solved, not once per optimisation interval, hence NumIntervalle = 0.
    const auto fillContext = Antares::Solver::Optimization::Simplex::LpFiller::buildFillContext(
      problemeHebdo,
      0);

    DumpSimulationTableAfterPostProcess(*table,
                                        problemeHebdo,
                                        fillContext,
                                        LegacyBlockOrigin(problemeHebdo, 0),
                                        tables->inactiveComponents.get());
}

} // namespace Antares::Optimization

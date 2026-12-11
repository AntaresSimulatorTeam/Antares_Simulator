// Copyright 2007-2026, RTE (https://www.rte-france.com)
// SPDX-License-Identifier: MPL-2.0

#pragma once

#include <optional>
#include <vector>

#include "antares/io/outputs/SimulationTable.h"
#include "antares/optimisation/linear-problem-api/ILinearProblemData.h"

struct PROBLEME_HEBDO;

namespace Antares::IO::Outputs
{
struct BlockOrigin;
}

namespace Antares::Data
{
class InactiveComponentsAnalyzer;
}

namespace Antares::Optimization
{

/**
 * \brief Read-only view of the solution a legacy fill should publish: primal
 * values (X) and constraint duals.
 *
 * Passed explicitly so a post-process dump can supply post-processed values
 * without mutating and restoring the solver state on PROBLEME_ANTARES_A_RESOUDRE.
 */
struct LegacySolution
{
    const std::vector<double>& primal;
    const std::vector<double>& duals;
};

/**
 * \brief Add the derived "extra outputs" of the legacy solver to the simulation
 * table.
 *
 * Iterates the study structure (areas, links, thermal clusters) hour by hour,
 * reading `solution` through the correspondence tables and study data straight
 * from problemeHebdo. problemeHebdo is non-const only because the correspondence
 * accessors expose indices as mutable references; nothing is written.
 *
 * \param inactiveComponents when set, suppresses rows for structurally inactive
 *        objects (see docs/architecture/legacy-extra-outputs.md §7).
 */
void AddLegacyExtraOutputs(IO::Outputs::SimulationTable& simulationTable,
                           PROBLEME_HEBDO& problemeHebdo,
                           const LegacySolution& solution,
                           const LinearProblem::Api::FillContext& fillContext,
                           const IO::Outputs::BlockOrigin& blockOrigin,
                           const Data::InactiveComponentsAnalyzer* inactiveComponents = nullptr);

} // namespace Antares::Optimization

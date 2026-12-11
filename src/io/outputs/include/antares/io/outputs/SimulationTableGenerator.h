// Copyright 2007-2026, RTE (https://www.rte-france.com)
// SPDX-License-Identifier: MPL-2.0

#pragma once
#include <string>

#include <antares/expressions/nodes/ExpressionsNodes.h>
#include <antares/optimisation/linear-problem-api/IAreaPriceProvider.h>
#include <antares/optimisation/linear-problem-api/ILinearProblemData.h>
#include <antares/study/system-model/component.h>
#include "antares/optimisation/linear-problem-api/linearProblem.h"

#include "SimulationTable.h"

namespace Antares::Solver
{
struct ModelerData;
}

namespace Antares::LinearProblem
{
class OptimEntityContainer;

namespace Api
{
class ILinearProblem;

class IMipSolution;
class FillContext;
} // namespace Api
} // namespace Antares::LinearProblem

namespace Antares::Optimization
{
class VariableDictionary;
}

namespace Antares::ModelerStudy::SystemModel
{
class Component;
}

namespace Antares::IO::Outputs
{
using BlockIndex = unsigned;       // 0-based index of an optimised block
using AbsoluteTimeStep = unsigned; // time step counted from the start of the year
using LocalTimeStep = unsigned;    // time step within the block being filled

struct TimeBlock
{
    BlockIndex block;
    std::optional<int> blockTimeIndex;
    std::optional<int> absoluteTimeIndex;
};

/// Position of an optimised block in time: its index, and the absolute time step of
/// its block time index 0. In the solver, block = the week counter from the start of
/// the simulation and firstTimeStep = PROBLEME_HEBDO::HeureDansLAnnee.
struct BlockOrigin
{
    BlockIndex block;
    AbsoluteTimeStep firstTimeStep;
};

/// Time indices of a simulation table row for a local time step of fillContext:
/// absolute = global time step, block time index = absolute - blockOrigin.firstTimeStep.
TimeBlock toTimeBlock(const LinearProblem::Api::FillContext& fillContext,
                      const BlockOrigin& blockOrigin,
                      LocalTimeStep localTimeStep);

LinearProblem::VariabilityType updateVariabilityIfShouldForceScenario(
  LinearProblem::VariabilityType variability,
  bool forceExportForScenarioIndex);

std::string BuildModelerConstraintName(const std::string& componentId,
                                       const std::string& cname,
                                       const std::optional<unsigned>& ts);

void addVariableEntries(SimulationTable& simulationTable,
                        const LinearProblem::Api::ILinearProblem& linearProblem,
                        const LinearProblem::Api::FillContext& fillContext,
                        const ModelerStudy::SystemModel::Component& component,
                        const LinearProblem::OptimEntityContainer& optimEntityContainer,
                        const BlockOrigin& blockOrigin,
                        unsigned year);

/**
 * Fill modeler outputs in the simulation table
 * @param simulationTable the simulation table to fill
 * @param linearProblem the linear problem containing the optimal solution
 * @param objectiveValue the overall objective value
 * @param modelerData
 * @param optimEntityContainer
 * @param components list of modeler components
 * @param dataSeries the input data series
 * @param fillContext the fill context used to fill the linear problem
 * @param blockOrigin the block that was optimized and its first absolute time step
 * @param forceExportForScenarioIndex set to true if you want to force the scenario index to be
 * exported for scenario-independent outputs (useful for hybrid mode)
 * @param areaPriceProvider dual value of legacy areas' balance equations, used to evaluate
 * GEMS extra-outputs referencing a hybrid area-connection's 'price' field. Null when no legacy
 * area is involved (full GEMS), in which case such a field always evaluates to 0.
 */
void FillSimulationTable(SimulationTable& simulationTable,
                         const LinearProblem::Api::ILinearProblem& linearProblem,
                         double objectiveValue,
                         const Solver::ModelerData& modelerData,
                         const LinearProblem::OptimEntityContainer& optimEntityContainer,
                         const LinearProblem::Api::FillContext& fillContext,
                         const BlockOrigin& blockOrigin,
                         bool forceExportForScenarioIndex = false,
                         const LinearProblem::Api::IAreaPriceProvider* areaPriceProvider = nullptr);
} // namespace Antares::IO::Outputs

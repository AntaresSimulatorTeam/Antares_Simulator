// Copyright 2007-2026, RTE (https://www.rte-france.com)
// SPDX-License-Identifier: MPL-2.0

#include "include/antares/checks/checksOnLPsolver.h"

#include <antares/exception/LoadingError.hpp>
#include <antares/logs/logs.h>
#include "antares/solver/utils/ortools_utils.h"

using namespace Antares;
using namespace Antares::Optimization;

namespace Antares::Check
{
static void isQuadraticSolverAvailable(const std::string& solverName,
                                       const std::list<std::string>& availableSolversList)
{
    bool found = std::ranges::find(availableSolversList, solverName) != availableSolversList.end();
    if (!found)
    {
        throw Error::InvalidSolver(solverName, toString(availableSolversList));
    }
}

static void checkForSolversExistence(const CmdLineOptimOptions& solverOptions)
{
    if (!isLinearSolverAvailable(solverOptions.linearSolver))
    {
        throw Error::InvalidSolver(solverOptions.linearSolver,
                                   toString(availableLinearSolversList()));
    }

    isQuadraticSolverAvailable(solverOptions.quadraticSolver, availableQuadraticSolversList());
}

static void checkSolverMILPoptionsConsistency(const CmdLineOptimOptions& solverOptions)
{
    if (solverOptions.linearSolver == "sirius")
    {
        throw Error::IncompatibleMILPOrtoolsSolver();
    }

    bool UserSuppliedParamsOptim1 = !solverOptions.lpSolverParamOptim1.empty();
    bool UserSuppliedParamsOptim2 = !solverOptions.lpSolverParamOptim2.empty();
    if (UserSuppliedParamsOptim1 || UserSuppliedParamsOptim2)
    {
        throw Error::UseMILPsolverWithWrongOptions();
    }
}

static void checkLinearSolverOptionsConsistency(const CmdLineOptimOptions& solverOptions)
{
    bool UserSuppliedParamsBothOptims = !solverOptions.linearSolverParameters.empty();
    bool UserSuppliedParamsOptim1 = !solverOptions.lpSolverParamOptim1.empty();
    bool UserSuppliedParamsOptim2 = !solverOptions.lpSolverParamOptim2.empty();

    if (UserSuppliedParamsBothOptims && (UserSuppliedParamsOptim1 || UserSuppliedParamsOptim2))
    {
        throw Error::IncompatibleLinearSolverParameters();
    }
}

static void checkQuadraticSolverExistence(const CmdLineOptimOptions& solverOptions)
{
    if (solverOptions.quadraticSolver == "sirius")
    {
        throw std::invalid_argument(
                 "Solver " + solverOptions.quadraticSolver
                 + " is not supported for quadratic problems optimization through MathOpt.");
    }
}

void checkSolverOptions(const CmdLineOptimOptions& solverOptions, bool milpRequired)
{
    checkForSolversExistence(solverOptions);
    checkLinearSolverOptionsConsistency(solverOptions);
    checkQuadraticSolverExistence(solverOptions);

    if (milpRequired)
    {
        checkSolverMILPoptionsConsistency(solverOptions);
    }

    logs.info() << "  :: solver " << solverOptions.linearSolver
                << " is used for linear problem resolution";

    logs.info() << "  :: solver " << solverOptions.quadraticSolver
                << " is used for quadratic problem resolution";

    logs.info() << "  :: Printing solver logs : " << (solverOptions.solverLogs ? "True" : "False");
}
} // namespace Antares::Check

// Copyright 2007-2026, RTE (https://www.rte-france.com)
// SPDX-License-Identifier: MPL-2.0

#include "antares/optimization-options/options.h"

#include "antares/optimization-options/extract_QP_params.h"

using namespace operations_research::math_opt;

namespace Antares::Optimization
{
static const std::string noParameter = SolveParameters{}.Proto().SerializeAsString();

QuadraticOptimOptions::QuadraticOptimOptions() = default;

QuadraticOptimOptions::~QuadraticOptimOptions() = default;

QuadraticOptimOptions::QuadraticOptimOptions(const QuadraticOptimOptions& other):
    SolverOptimOptions(other)
{
    if (other.solverParameters)
    {
        solverParameters = std::make_unique<operations_research::math_opt::SolveParameters>(
          *other.solverParameters);
    }
}

QuadraticOptimOptions& QuadraticOptimOptions::operator=(const QuadraticOptimOptions& other)
{
    if (this != &other)
    {
        SolverOptimOptions::operator=(other);
        if (other.solverParameters)
        {
            solverParameters = std::make_unique<operations_research::math_opt::SolveParameters>(
              *other.solverParameters);
        }
        else
        {
            solverParameters.reset();
        }
    }
    return *this;
}

QuadraticOptimOptions::QuadraticOptimOptions(QuadraticOptimOptions&&) noexcept = default;

QuadraticOptimOptions& QuadraticOptimOptions::operator=(QuadraticOptimOptions&&) noexcept = default;

OptimizationOptions::OptimizationOptions() = default;

OptimizationOptions::~OptimizationOptions() = default;

OptimizationOptions::OptimizationOptions(const OptimizationOptions& other) = default;

OptimizationOptions& OptimizationOptions::operator=(const OptimizationOptions& other) = default;

OptimizationOptions::OptimizationOptions(OptimizationOptions&&) noexcept = default;

OptimizationOptions& OptimizationOptions::operator=(OptimizationOptions&&) noexcept = default;

bool QuadraticOptimOptions::hasSolverParameters() const
{
    return solverParameters && solverParameters->Proto().SerializeAsString() != noParameter;
}

void OptimizationOptions::initializeWith(const CmdLineOptimOptions& cmdLineOptimOptions)
{
    // Do solvers log their own messaqes
    solverLogs = cmdLineOptimOptions.solverLogs || solverLogs;
    firstOptimOptions.solverLogs = solverLogs;
    secondOptimOptions.solverLogs = solverLogs;
    quadraticOptimOptions.solverLogs = solverLogs;

    // Solver names
    firstOptimOptions.solverName = cmdLineOptimOptions.linearSolver;
    secondOptimOptions.solverName = cmdLineOptimOptions.linearSolver;
    quadraticOptimOptions.solverName = cmdLineOptimOptions.quadraticSolver;

    // Storing basis or giving solver a basis, depending on optimization (first or second)
    firstOptimOptions.solverUsesBasis = cmdLineOptimOptions.useOptim1BasisInNextWeek;
    firstOptimOptions.solverExportsBasis = cmdLineOptimOptions.useOptim1BasisInNextWeek
                                           || cmdLineOptimOptions.useOptim1BasisInOptim2;
    secondOptimOptions.solverUsesBasis = cmdLineOptimOptions.useOptim1BasisInOptim2;

    // Linear solver parameters
    if (cmdLineOptimOptions.linearSolverParameters.empty())
    {
        firstOptimOptions.solverParameters = cmdLineOptimOptions.lpSolverParamOptim1;
        secondOptimOptions.solverParameters = cmdLineOptimOptions.lpSolverParamOptim2;
    }
    else
    {
        firstOptimOptions.solverParameters = cmdLineOptimOptions.linearSolverParameters;
        secondOptimOptions.solverParameters = cmdLineOptimOptions.linearSolverParameters;
    }

    // Quadratic solver parameters
    quadraticOptimOptions.solverParameters = std::make_unique<
      operations_research::math_opt::SolveParameters>(
      extractQPparams(cmdLineOptimOptions.quadraticSolverParameters));
}
} // namespace Antares::Optimization

// Copyright 2007-2026, RTE (https://www.rte-france.com)
// SPDX-License-Identifier: MPL-2.0

#pragma once
#include <memory>
#include <string>

// Forward declaration to avoid including OR-Tools header in this widely-included file
namespace operations_research::math_opt
{
class SolveParameters;
}

namespace Antares::Optimization
{
struct SolverOptimOptions
{
    std::string solverName = "sirius";
    bool solverLogs = false;
};

struct LinearOptimOptions: SolverOptimOptions
{
    std::string solverParameters;
    // Reusing basis of first optimization (in case we have 2 weekly
    // linear optimizations [not MILP])
    bool solverUsesBasis = false;
    bool solverExportsBasis = false;
};

struct QuadraticOptimOptions: SolverOptimOptions
{
    // Using pointer to avoid including OR-Tools header in this widely-included file
    std::unique_ptr<operations_research::math_opt::SolveParameters> solverParameters;

    // Explicitly define special members in .cpp to handle incomplete type
    QuadraticOptimOptions();
    ~QuadraticOptimOptions();
    QuadraticOptimOptions(QuadraticOptimOptions&&) noexcept;
    QuadraticOptimOptions& operator=(QuadraticOptimOptions&&) noexcept;

    // Delete copy operations since unique_ptr is move-only
    QuadraticOptimOptions(const QuadraticOptimOptions&) = delete;
    QuadraticOptimOptions& operator=(const QuadraticOptimOptions&) = delete;

    bool hasSolverParameters() const;
};

struct CmdLineOptimOptions
{
    std::string linearSolver = "sirius";
    std::string linearSolverParameters;
    std::string lpSolverParamOptim1;
    std::string lpSolverParamOptim2;
    bool useOptim1BasisInNextWeek = true;
    bool useOptim1BasisInOptim2 = true;
    std::string quadraticSolver = "sirius";
    std::string quadraticSolverParameters;
    bool solverLogs = false;
};

enum class ExportBehavior
{
    // Never export structure problems
    Never,
    // Export once, on the first call
    Once,
    // Always export the structure problems
    Always
};

class OptimizationOptions final
{
public:
    OptimizationOptions();
    ~OptimizationOptions();
    OptimizationOptions(OptimizationOptions&&) noexcept;
    OptimizationOptions& operator=(OptimizationOptions&&) noexcept;

    // Delete copy operations since QuadraticOptimOptions is move-only
    OptimizationOptions(const OptimizationOptions&) = delete;
    OptimizationOptions& operator=(const OptimizationOptions&) = delete;

    void initializeWith(const CmdLineOptimOptions& cmdLineOptimOptions);

    LinearOptimOptions firstOptimOptions;
    LinearOptimOptions secondOptimOptions;
    QuadraticOptimOptions quadraticOptimOptions;
    bool solverLogs = false;
    ExportBehavior exportBehavior = ExportBehavior::Never;
};
} // namespace Antares::Optimization
